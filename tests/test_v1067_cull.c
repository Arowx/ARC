/* ARC 0.10.67 self-test: culling (src/arc_cull.c): the picture is the same with it and without, over random heaps of walls, shapes,
   posed meshes, glass, outlines, silhouettes, shadows and cameras; and it does leave things out. Included by test_core.c. */
static arc_mesh p67_cube, p67_ball, p67_pole; static struct { arc_mesh m; arc_m4 at; uint32_t c; int kind; } p67_o[260]; static int p67_n; static arc_camera p67_cam; static bool p67_sun; static arc_texture p67_t;
static void p67_cull(const char *what) { const char *a[2] = { "cull", what }; arc__cull_command(2, a); }
static void p67_scene(int k) {
    arc_rng r; arc_rng_seed(&r, (uint64_t)k + 5, 67); p67_n = 0; p67_sun = k % 3 == 1;
    #define P67_R(a, b) arc_rng_rangef(&r, a, b)
    for (int i = 0; i < 260; i++) {
        bool wall = i < 60, d = arc_rng_float(&r) < 0.5f; arc_v3 at = arc_v3_make(P67_R(-20, 20), P67_R(0, 2.5f), P67_R(-20, 20)); float s = P67_R(0.1f, 1);
        arc_v3 size = wall ? arc_v3_make(d ? P67_R(3, 12) : 0.3f, P67_R(3, 7), d ? 0.3f : P67_R(3, 12)) : arc_v3_make(s, P67_R(0.1f, 1.2f), i % 13 == 0 ? -s : s);
        p67_o[p67_n].m = wall || i % 3 == 0 ? p67_cube : i % 3 == 1 ? p67_ball : p67_pole; p67_o[p67_n].at = arc_m4_trs_y(at, wall && k % 2 ? 0 : P67_R(0, 6), size); p67_o[p67_n].c = arc_rng_u32(&r) & 0xFFFFFF; p67_o[p67_n++].kind = wall ? 0 : i % 9;
    }
    arc_v3 eye = arc_v3_make(P67_R(-16, 16), P67_R(0.5f, 3), P67_R(-16, 16)); p67_cam = (arc_camera){ eye, arc_v3_add(eye, arc_v3_make(P67_R(-1, 1), P67_R(-0.4f, 0.3f), P67_R(-1, 1))), { 0, 1, 0 }, P67_R(0.5f, 1.4f), k % 6 == 5 ? P67_R(8, 25) : 0, P67_R(0.02f, 0.3f), P67_R(60, 200) };
    #undef P67_R
}
static void p67_draw(void) {
    arc_target_begin(p67_t, true, 0xFF203050); arc_set_camera(&p67_cam); arc_set_light(arc_v3_make(0.5f, 1, 0.4f), 0xFFFFFF, 0x606060); arc_set_shadows(arc_v3_make(0, 0, 0), p67_sun ? 24.0f : 0, 256); arc_draw_box(arc_v3_make(-30, -0.2f, -30), arc_v3_make(30, 0, 30), 0x406040);
    for (int i = 0; i < p67_n; i++) {
        arc_mesh_style s; memset(&s, 0, sizeof s); s.tint = p67_o[i].c; int k = p67_o[i].kind; if (k == 6) { s.outline = 0.05f; s.outline_rgb = 0xFF8000; } else if (k == 7) s.transparency = 0.5f; else if (k == 8) s.xray = 0.6f;
        if (k >= 6) arc_draw_mesh_styled(p67_o[i].m, p67_o[i].at, &s); else arc_draw_mesh(p67_o[i].m, p67_o[i].at, p67_o[i].c);
    }
    for (int i = 0; i < 8; i++) { arc_pose p; arc_anim_layer L = { 0, 0.13f * (float)i, 1, true }; arc_anim_pose(tanim, &L, 1, &p); arc_draw_mesh_posed(tskin, arc_m4_trs_y(arc_v3_make(-14 + 4 * (float)i, 0.2f, (float)((i * 5) % 7 - 3) * 3), (float)i, arc_v3_make(1, 1, 1)), 0xFFFFFF, tanim, &p); }
    arc_set_shadows(arc_v3_make(0, 0, 0), 0, 0); arc_target_end();
}
static uint8_t *p67_shot(void) { arc__gfx_begin(); p67_draw(); arc__gfx_end(true); size_t n = 160 * 96 * 4; uint8_t *p = (uint8_t *)malloc(n); memcpy(p, arc__textures[p67_t.id].rgba, n); return p; }
static void v1067_tick(int f) {
    if (f != 15) return;   /* (between frames: it draws its own) */
    p67_cube = arc_mesh_cube(0xFFFFFF); p67_ball = arc_mesh_sphere(0xFFFFFF, 10); p67_pole = arc_mesh_cylinder(0xFFFFFF, 10); p67_t = arc_target_create(160, 96, false);
    arc_set_occlusion_culling(true); CHECK(arc_occlusion_culling()); long all = 0, out = 0, hid = 0, less = 0; int differ = 0, worst = 0;
    for (int k = 0; k < 24; k++) {
        p67_scene(k); p67_cull("off"); uint8_t *a = p67_shot(); int tris = arc_stats().triangles; CHECK(arc_stats().hidden == 0 && arc_stats().out_of_view == 0); p67_cull("on"); uint8_t *b = p67_shot(); arc_gfx_stats s = arc_stats();
        all += s.instances; out += s.out_of_view; hid += s.hidden; less += tris - s.triangles; int d = 0; for (int i = 0; i < 160 * 96; i++) d += memcmp(a + i * 4, b + i * 4, 3) != 0; differ += d > 0; worst = arc_maxi(worst, d); free(a); free(b);
    }
    if (differ > 1 || worst > 2) printf("ARC note cull: %d views differ, by up to %d pixels\n", differ, worst);
    CHECK(differ <= 1 && worst <= 2);   /* (a slit of one pixel may lose what is right behind it) */
    CHECK(out > all / 3 && hid > all / 20 && less > 10000);
    /* a wall right in front hides all behind it, but not when it is told not to; its shadow-casting is another matter (above) */
    p67_n = 0; for (int i = 0; i < 40; i++) { p67_o[p67_n].m = i ? p67_ball : p67_cube; p67_o[p67_n].at = arc_m4_trs_y(arc_v3_make(i ? (float)(i % 8) - 3.5f : 0, 1 + (float)(i / 8) * 0.3f, i ? 6.0f : 2.0f), 0, i ? arc_v3_make(0.4f, 0.4f, 0.4f) : arc_v3_make(12, 8, 0.2f)); p67_o[p67_n].c = 0xFFFFFF; p67_o[p67_n++].kind = 0; }
    p67_cam = (arc_camera){ { 0, 1.5f, -4 }, { 0, 1.5f, 0 }, { 0, 1, 0 }, 1.0f, 0, 0.1f, 100 }; free(p67_shot()); CHECK(arc_stats().hidden >= 39);
    arc_mesh_set_occluder(p67_cube, -1); free(p67_shot()); CHECK(arc_stats().hidden == 0); arc_mesh_set_occluder(p67_cube, 0);
    p67_cam.eye.z = 1.5f; p67_cam.target.z = 9; p67_o[0].at.m[14] = 1.7f; free(p67_shot()); CHECK(arc_stats().hidden >= 39);   /* the wall across the near plane */
    /* holes: a texture with some is no wall */
    static uint8_t px[4 * 4 * 4]; memset(px, 255, sizeof px); arc_texture t = arc_texture_create(4, 4, px, 0); arc_mesh_set_texture(p67_cube, t); free(p67_shot()); CHECK(arc_stats().hidden >= 39); px[3] = 0; arc_texture_update(t, px); free(p67_shot()); CHECK(arc_stats().hidden == 0);
    arc_mesh_set_texture(p67_cube, (arc_texture){ 0 }); arc_texture_destroy(t); arc_set_occlusion_culling(false); p67_cam.eye.z = -4; p67_cam.target.z = 0; free(p67_shot()); CHECK(arc_stats().hidden == 0);
    arc__gfx_begin(); arc__gfx_end(false);
}

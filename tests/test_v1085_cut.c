/* ARC 0.10.85 self-test: temporal anti-aliasing starts afresh when the camera jumps or spins round (nothing of the old view stays), but not when it moves on; how easily animals are
   scared can be scaled; "no snow" paints none. Included by test_core.c (after test_v1069_taa.c). */
static arc_v3 p85_eye, p85_to;
static void p85_shot(arc_texture t, uint8_t *out) {
    arc__gfx_begin(); arc_target_begin(t, true, 0xFF80A0C0); arc_camera c = { p85_eye, p85_to, { 0, 1, 0 }, 0.9f, 0, 0.1f, 60 }; arc_set_camera(&c); arc_draw_box(arc_v3_make(-20, -0.2f, -20), arc_v3_make(20, 0, 20), 0x406040);
    for (int i = 0; i < 9; i++) arc_draw_mesh(p67_cube, arc_m4_trs_y(arc_v3_make((float)i * 0.7f - 2.8f, 0.9f, (float)(i % 3)), 0.3f * (float)i, arc_v3_make(0.25f, 1.8f, 0.25f)), i & 1 ? 0xE0E0E0 : 0x202028);
    arc_target_end(); arc__gfx_end(true); memcpy(out, arc__textures[t.id].rgba, 160 * 96 * 4);
}
static void v1085_tick(int f) {
    if (f != 18) return;
    size_t n = 160 * 96 * 4; uint8_t *a = (uint8_t *)malloc(n), *b = (uint8_t *)malloc(n); bool live = arc__taa_live; arc__taa_live = true;
    for (int way = 0; way < 3; way++) {   /* 0 spins round, 1 jumps, 2 walks a step */
        arc_texture t = arc_target_create(160, 96, false), fresh = arc_target_create(160, 96, false); arc_post p = { .taa = true }; CHECK(arc_target_set_post(t, &p) && arc_target_set_post(fresh, &p));
        p85_eye = arc_v3_make(0, 1.6f, -5); p85_to = arc_v3_make(0.3f, 1, 0); for (int i = 0; i < 5; i++) p85_shot(t, a);
        if (way == 0) p85_to = arc_v3_make(-6, 1, -5); else if (way == 1) { p85_eye.z = 7; p85_eye.x = 1; p85_to.z = 12; } else p85_eye.x += 0.12f;
        p85_shot(t, a); p85_shot(fresh, b); CHECK((memcmp(a, b, n) == 0) == (way < 2));
        arc_target_set_post(t, NULL); arc_target_set_post(fresh, NULL); arc_texture_destroy(t); arc_texture_destroy(fresh);
    }
    arc__taa_live = live; free(a); free(b);
    /* a negative radius: so many times what each kind allows */
    static float h[65 * 65]; for (int i = 0; i < 65 * 65; i++) h[i] = 3; arc_terrain_desc td; memset(&td, 0, sizeof td); td.heights = h; td.samples_x = td.samples_z = 65; td.size_x = td.size_z = 120; td.origin = arc_v3_make(-60, 0, -60); arc_terrain t = arc_terrain_create(&td);
    int ran[3]; for (int k = 0; k < 3; k++) {
        arc_fauna_desc d; memset(&d, 0, sizeof d); d.terrain = t; d.seed = 5; d.group_count = 1; d.group[0].kind = ARC_ANIMAL_DEER; d.group[0].count = 1; arc_fauna w = arc_fauna_create(&d); arc_animal q; CHECK(arc_fauna_animal(w, 0, &q));
        arc_fauna_scare(w, arc_v3_make(q.pos.x + 7, q.pos.y, q.pos.z), k == 0 ? 0 : k == 1 ? -0.25f : -1.5f); arc_fauna_animal(w, 0, &q); ran[k] = q.scared; arc_fauna_destroy(w);
    }
    CHECK(ran[0] && !ran[1] && ran[2]);
    arc_land_desc ld; memset(&ld, 0, sizeof ld); arc_texture l[4]; arc_land_textures(ARC_LOOK_GREEN, 1, l); for (int i = 0; i < 4; i++) { td.layers[i] = l[i]; td.layer_scale[i] = 0.2f; } td.layer_count = 4; arc_terrain g = arc_terrain_create(&td); arc_land_paint(g, ARC_LOOK_GREEN, 1, 0, -1);
    float snow = 0; for (int i = 0; i < 400; i++) snow = fmaxf(snow, arc_terrain_layer_weight(g, (float)(i % 20) * 5 - 48, (float)(i / 20) * 5 - 48, 3)); CHECK(snow < 0.01f);
    for (int i = 0; i < 4; i++) arc_texture_destroy(l[i]);
    arc_terrain_destroy(g); arc_terrain_destroy(t);
}

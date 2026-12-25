/* ARC 0.10.46 self-test: light grids (arc_lightgrid.c). The baked light itself, on every renderer, is in test_post.c
   (L_LGSKY..L_LGBOUNCE). Included by test_core.c (after test_v1045.c). */
static void v1046_init(void) {
    CHECK(ARC_HAS_LIGHT_GRID == 1046);
    arc_light_grid_desc d; memset(&d, 0, sizeof d);
    CHECK(arc_light_grid_create(&d).id == 0 && arc_light_grid_create(NULL).id == 0);   /* a box of no size */
    d.max = arc_v3_make(100, 10, 100); d.spacing = 1;                                   /* 100,000 probes: the spacing grows */
    arc_light_grid g = arc_light_grid_create(&d); CHECK(g.id != 0 && !arc_light_grid_ready(g) && !arc_light_grid_save(g, "never.arcg"));
    arc_set_light_grid(g, 1); arc_light_grid_destroy(g); arc_light_grid_destroy(g); arc_set_light_grid((arc_light_grid){ 0 }, 1);
    /* a file: one probe in white light seen nowhere near a wall */
    enum { N = 44 + 16 * 26 * 4 }; static uint8_t b[N]; uint32_t h[5] = { 0x47435241u, 1, 1, 1, 1 }; float box[6] = { 0, 0, 0, 2, 2, 2 };
    memcpy(b, h, 20); memcpy(b + 20, box, 24); for (int i = 44; i < N; i += 4) { b[i] = b[i + 1] = b[i + 2] = 255; b[i + 3] = 16; }
    g = arc__lg_from_memory(b, N); CHECK(arc_light_grid_ready(g)); arc_light_grid_destroy(g);
    bool refused = true;
    for (int n = 0; n < N; n += 7) if (arc__lg_from_memory(b, (size_t)n).id) refused = false;   /* cut short */
    b[8] = 200; if (arc__lg_from_memory(b, N).id) refused = false;                              /* more probes than the file holds */
    b[8] = 1; b[4] = 9; if (arc__lg_from_memory(b, N).id) refused = false;                      /* another version */
    CHECK(refused);
    /* the lookup: that probe's light in its box, fading out outside */
    b[4] = 1; float k[16] = { 1, 1, 1, 1, 0.5f, 0.5f, 0.5f, 1, 1, 1, 1, 1, 16, 26, 5.2f, 2 }, c[3];
    CHECK(arc__lg_sample(k, b + 44, arc_v3_make(0.1f, 1, 1.9f), arc_v3_make(0, 1, 0), c) == 1 && fabsf(c[0] - 1) < 0.01f);
    CHECK(fabsf(arc__lg_sample(k, b + 44, arc_v3_make(3, 1, 1), arc_v3_make(0, 1, 0), c) - 0.5f) < 0.01f);
    CHECK(arc__lg_sample(k, b + 44, arc_v3_make(4.1f, 1, 1), arc_v3_make(0, 1, 0), c) == 0);
}

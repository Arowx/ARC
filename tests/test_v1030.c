/* ARC 0.10.30 self-test: GPU-resident instance buffers (CubeMark #26 option 3). The pictures (resident draws match
   arc_draw_mesh_instances: software renderer exactly, GL but for depth ties; shadows, part ranges, draw tint,
   mirrored copies) are compared by hand with a headless game; here the buffer calls' edges. Included by test_core.c. */
static void v1030_init(void) {
    arc_m4 ms[3] = { arc_m4_identity(), arc_m4_translate(arc_v3_make(2, 0, 0)), arc_m4_scale(arc_v3_make(-1, 1, 1)) };
    uint32_t ts[3] = { 0xFF0000, 0x00FF00, 0x0000FF };
    arc_instances none = arc_instances_create(ms, ts, 0); CHECK(none.id == 0);
    CHECK(arc_instances_create(NULL, ts, 3).id == 0);
    arc_instances b = arc_instances_create(ms, ts, 3);
    if (arc__gfx && arc__gfx->ibuf_create) {
        CHECK(b.id != 0 && arc_instances_count(b) == 3);
        arc_instances_update(b, 2, ms, NULL, 5);    /* cut off at the end: no harm */
        arc_instances_update(b, -1, ms, NULL, 1);   /* outside: nothing */
        arc_instances_update(b, 9, ms, NULL, 1);
        arc_instances c = arc_instances_create(ms, NULL, 1); CHECK(c.id != 0 && c.id != b.id);
        arc_instances_destroy(c); CHECK(arc_instances_count(c) == 0);
        arc_instances_destroy(c);                    /* twice: nothing */
    }
    arc_draw_instances((arc_mesh){ 0 }, b, 0, 3, 0);   /* outside a frame / not a mesh: nothing */
    arc_instances_destroy(b); CHECK(arc_instances_count(b) == 0);
    arc_instances_update(b, 0, ms, ts, 1);              /* a destroyed buffer: nothing */
    CHECK(arc_instances_count((arc_instances){ 99999 }) == 0);
    CHECK(ARC_HAS_GPU_INSTANCES == 1030);
}

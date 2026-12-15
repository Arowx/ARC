/* ARC 0.10.29 self-test: vsync switched at run time, and many mesh instances (CubeMark #27, #26 options 1 and 2).
   The pictures (bulk draws match single draws pixel for pixel) are compared by hand with a headless game; here the
   calls' edges: nothing drawn outside a frame, nothing for n <= 0 or NULL. Included by test_core.c. */
static void v1029_init(void) {
    bool was = arc_vsync();
    arc_set_vsync(false); CHECK(!arc_vsync());
    arc_set_vsync(true); CHECK(arc_vsync());
    arc_set_vsync(was);
    arc_draw_mesh_instances((arc_mesh){ 0 }, NULL, NULL, 5);   /* no models: nothing */
    arc_m4 m = arc_m4_identity();
    arc_draw_mesh_instances((arc_mesh){ 0 }, &m, NULL, 0);     /* none */
    arc_draw_mesh_instances((arc_mesh){ 0 }, &m, NULL, 1);     /* not a mesh: nothing */
    CHECK(arc_stats().dropped == 0);
    CHECK(ARC_HAS_MANY_INSTANCES == 1029 && ARC_HAS_VSYNC_SWITCH == 1029);
}

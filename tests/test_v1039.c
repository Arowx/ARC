/* ARC 0.10.39 self-test: a flow goal inside a blocked area means "next to it" on every side; the UI's widget list
   between ticks is the tick just played. Included by test_core.c (after test_v1037.c). */
static int v1039_panel;   /* which pretend panel the UI tick builds */
static void v1039_build(void) {
    arc_ui_begin(v1039_panel ? "Second" : "First", 10, 10, 200);
    arc_ui_button(v1039_panel ? "Two" : "One");
    arc_ui_end();
}
static void v1039_step(void) { arc__input_test_step(); arc__ui_tick_begin(); v1039_build(); arc__ui_tick_end(); }
static void v1039_init(void) {
    /* a 6 x 6 building in a 40 x 40 grid; goal its centre, radius 0: the cells touching it on all four sides */
    arc_flow f = arc_flow_create(40, 40, arc_v3_make(0, 0, 0), 1.0f, 4);
    arc_flow_block_box(f, 10, 10, 16, 16, true);
    int k = arc_flow_field(f, arc_v3_make(13.0f, 0, 13.0f), 0);
    CHECK(arc_flow_distance(f, k, arc_v3_make(9.5f, 0, 13.5f)) == 0.0f);    /* west */
    CHECK(arc_flow_distance(f, k, arc_v3_make(16.5f, 0, 12.5f)) == 0.0f);   /* east */
    CHECK(arc_flow_distance(f, k, arc_v3_make(13.5f, 0, 9.5f)) == 0.0f);    /* north */
    CHECK(arc_flow_distance(f, k, arc_v3_make(11.5f, 0, 16.5f)) == 0.0f);   /* south */
    CHECK(arc_flow_distance(f, k, arc_v3_make(16.5f, 0, 16.5f)) == 0.0f);   /* the corner */
    CHECK(arc_flow_distance(f, k, arc_v3_make(7.5f, 0, 13.5f)) == 2.0f);    /* two cells out: not there yet */
    /* a radius is measured from the building's edge, not from its centre */
    int k2 = arc_flow_field(f, arc_v3_make(13.0f, 0, 13.0f), 3.0f);
    CHECK(arc_flow_distance(f, k2, arc_v3_make(7.5f, 0, 13.5f)) == 0.0f);
    CHECK(arc_flow_distance(f, k2, arc_v3_make(6.5f, 0, 13.5f)) == 1.0f);
    /* an open goal is as before: the radius round the goal cell */
    int k3 = arc_flow_field(f, arc_v3_make(30.5f, 0, 30.5f), 0);
    CHECK(arc_flow_distance(f, k3, arc_v3_make(30.5f, 0, 30.5f)) == 0.0f && arc_flow_distance(f, k3, arc_v3_make(31.5f, 0, 30.5f)) == 1.0f);
    /* a crowd unit sent "to the building" from the far east stops at the east wall, not round the other side */
    arc_crowd_unit u[1]; memset(u, 0, sizeof u);
    u[0].pos = arc_v3_make(30.5f, 0, 13.0f); u[0].radius = 0.4f; u[0].speed = 5.0f; u[0].mask = 1;
    static arc_spatial hs; arc_spatial_init(&hs, arc_perm(), 8, 2.0f, 0, 0, 40, 40);
    arc_crowd_order(u, (int[]){ 0 }, 1, arc_flow_field(f, arc_v3_make(13.0f, 0, 13.0f), 0));
    for (int t = 0; t < 600 && !u[0].arrived; t++) { arc_crowd_update(u, 1, f, &hs, NULL, 1.0f / 60.0f); arc_arena_reset(arc_frame()); }
    CHECK(u[0].arrived && u[0].pos.x > 16.0f && u[0].pos.x < 18.0f);
    arc_flow_destroy(f);
    /* the UI list between ticks: the tick just played (0.10.39), so a panel that tick opened is there at once */
    v1039_panel = 0; v1039_step(); v1039_step();
    float x, y;
    CHECK(arc__ui_find("One", &x, &y) && !arc__ui_find("Two", &x, &y));
    v1039_panel = 1; v1039_step();
    CHECK(arc__ui_find("Two", &x, &y) && !arc__ui_find("One", &x, &y));
    v1039_step();   /* (and stays) */
    CHECK(arc__ui_find("Two", &x, &y));
}

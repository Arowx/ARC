/* ARC 0.10.27 self-test: mouse look between ticks and the raw mouse (Echo Meridian), the larger var table (MOLTEN
   BREACH), the cutaway cap colour (Moonbase Raid). Headless there is no platform mouse: arc_mouse_pending() stays
   (0, 0) whatever arrives, and the movement goes to the next tick's arc_mouse_delta() as before, so replays and
   rewinds cannot depend on frame timing. Included by test_core.c. */
static void v1027_init(void) {
    /* pending: nothing headless, captured or not, even with movement waiting for the next tick */
    bool was = arc_mouse_captured();
    arc_mouse_capture(true);
    arc__input_mouse_rel(12, -5);
    arc_v2 p = arc_mouse_pending(); CHECK(p.x == 0 && p.y == 0);
    CHECK(!arc_mouse_raw());   /* (headless: no raw input) */
    arc_mouse_capture(was);
    arc__input_mouse_rel(-12, 5);   /* (put the mouse back) */
    /* the FIRST rig with look_pending: the same camera as without it headless (pending is 0) */
    arc_cam_rig r = { .kind = ARC_RIG_FIRST, .target = { 0, 1.6f, 0 }, .yaw = 0.5f, .pitch = 0.2f };
    arc_cam_rig_update(&r, 0);
    arc_camera a = arc_cam_rig_camera(&r);
    r.look_pending = 0.003f;
    arc_camera b = arc_cam_rig_camera(&r);
    CHECK(fabsf(a.target.x - b.target.x) < 1e-6f && fabsf(a.target.y - b.target.y) < 1e-6f && fabsf(a.target.z - b.target.z) < 1e-6f);
    /* the var table: 1024 slots */
    CHECK(ARC_VARS_MAX == 1024);
    static float v; arc_var("selftest.v1027", &v, 2.5f);
    CHECK(arc_var_get("selftest.v1027") == 2.5f);
    /* the cap colour lasts until changed; 0 = the default; no crash with no cutaway on */
    arc_set_cutaway_cap(0x102030); arc_set_cutaway_cap(0);
    CHECK(ARC_HAS_CUTAWAY_CAP == 1027 && ARC_HAS_MOUSE_PENDING == 1027);
}

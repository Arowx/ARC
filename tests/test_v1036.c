/* ARC 0.10.36 self-test: the RTS camera rig, selection, the minimap's mapping (RTS request #37). Input, bars and the
   minimap's drawing are checked in samples/rts (tests/rts_check.md). Included by test_core.c (after test_v1035.c). */
static void v1036_init(void) {
    CHECK(ARC_HAS_RTS_UI == 1036 && ARC_RIG_RTS == 5);
    /* defaults: zoom 12, a ninth of the way from pitch_near 0.9 to pitch_far 1.25; the eye behind the target as yaw says; bounds hold the target */
    arc_cam_rig r; memset(&r, 0, sizeof r);
    r.kind = ARC_RIG_RTS; r.target = arc_v3_make(10, 0, 10); r.yaw = 3.14159265f; r.has_bounds = true;
    r.bounds[0] = 0; r.bounds[1] = 0; r.bounds[2] = 100; r.bounds[3] = 100;
    arc_cam_rig_update(&r, 1.0f / 60.0f);
    CHECK(feq(r.zoom_now, 12.0f) && feq(r.pitch_now, 0.9f + 0.35f * 6.0f / 54.0f));   /* (pitch_near is at zoom_min, 6) */
    CHECK(r.eye_now.z > 10.0f && feq(r.eye_now.x, 10.0f) && r.eye_now.y > 8.0f);   /* yaw pi looks toward -z: eye at +z */
    float d = sqrtf((r.eye_now.x - 10) * (r.eye_now.x - 10) + r.eye_now.y * r.eye_now.y + (r.eye_now.z - 10) * (r.eye_now.z - 10));
    CHECK(d > 11.99f && d < 12.01f);
    r.zoom = 1000; r.target = arc_v3_make(-50, 0, 500);
    for (int t = 0; t < 600; t++) arc_cam_rig_update(&r, 1.0f / 60.0f);
    CHECK(r.zoom_now > 59.9f && r.zoom_now <= 60.0f && r.pitch_now > 1.24f && r.target_now.x == 0 && r.target_now.z == 100);
    arc_camera c = arc_cam_rig_camera(&r);
    CHECK(c.fov_y > 0 && c.eye.y > 50.0f);
    /* the other rigs keep their defaults */
    arc_cam_rig o; memset(&o, 0, sizeof o); o.kind = ARC_RIG_TOPDOWN; arc_cam_rig_update(&o, 0.016f);
    CHECK(feq(o.eye_now.y, 30.0f));
    /* selection through an explicit camera: a box round the centre takes the near points, a click the one under it */
    r.zoom = 12; r.target = arc_v3_make(50, 0, 50); arc_cam_rig_snap(&r); arc_cam_rig_update(&r, 0.016f);
    c = arc_cam_rig_camera(&r);
    arc_v3 pos[5] = { { 50, 0, 50 }, { 51, 0, 50 }, { 49, 0, 49 }, { 90, 0, 90 }, { 50, 0, 50.2f } };
    float rad[5] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
    int out[8];
    int k = arc_select_box_ex(&c, 1280, 720, arc_v2_make(400, 160), arc_v2_make(880, 560), pos, rad, 5, out, 8);
    CHECK(k == 4 && out[0] == 0 && out[1] == 1 && out[2] == 2 && out[3] == 4);
    CHECK(arc_select_box_ex(&c, 1280, 720, arc_v2_make(880, 560), arc_v2_make(400, 160), pos, rad, 5, out, 2) == 4 && out[1] == 1);
    arc_v2 s1; CHECK(arc_camera_to_screen(&c, 1280, 720, pos[1], &s1));
    CHECK(arc_select_pick_ex(&c, 1280, 720, s1, pos, rad, 5) == 1);
    CHECK(arc_select_pick_ex(&c, 1280, 720, arc_v2_make(5, 5), pos, rad, 5) == -1);
    arc_v2 s4; CHECK(arc_camera_to_screen(&c, 1280, 720, pos[4], &s4));
    int p4 = arc_select_pick_ex(&c, 1280, 720, s4, pos, rad, 5);
    CHECK(p4 == 4 || p4 == 0);   /* (two overlapping: the nearer along the ray) */
    /* minimap: x0, z0 top left */
    arc_minimap m; memset(&m, 0, sizeof m); m.x0 = 0; m.z0 = 0; m.x1 = 128; m.z1 = 64;
    arc_v3 w;
    CHECK(arc_minimap_to_world(&m, 10, 20, 200, 100, arc_v2_make(10 + 180, 20 + 10), &w) && feq(w.x, 115.2f) && feq(w.z, 6.4f));
    CHECK(!arc_minimap_to_world(&m, 10, 20, 200, 100, arc_v2_make(5, 30), &w));
}

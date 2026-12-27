/* ARC 0.10.63 self-test: vehicles (src/arc_vehicle.c). Included by test_core.c after test_v1062_hulls.c, whose helpers it uses;
   v1063_init() runs in init. tests/det_scenarios.h has the same-on-every-machine check. */
static arc_hull v1063_shape(void) {
    arc_v3 p[12]; for (int i = 0; i < 8; i++) p[i] = arc_v3_make(i & 1 ? 0.85f : -0.85f, i & 2 ? 0.45f : -0.05f, i & 4 ? 2.0f : -2.0f);
    for (int i = 0; i < 4; i++) p[8 + i] = arc_v3_make(i & 1 ? 0.6f : -0.6f, 0.95f, i & 2 ? 0.5f : -1.0f);
    return arc_hull_create(p, 12);
}
static int v1063_car(arc_physics w, arc_hull h, arc_v3 at, arc_quat q, arc_vehicle_desc d, int *body) {
    d.body = *body = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_HULL, .hull = h, .pos = at, .rot = q, .mass = 1200 }); d.wheels = 4;
    for (int i = 0; i < 4; i++) d.wheel[i] = (arc_wheel_desc){ .pos = { i & 1 ? -0.8f : 0.8f, 0, i < 2 ? 1.3f : -1.3f }, .radius = 0.35f, .steer = i < 2 ? 1.0f : 0, .drive = i >= 2 };
    return arc_physics_add_vehicle(w, &d);
}
static void v1063_go(arc_physics w, int v, float throttle, float steer, float hand, int steps) { for (int i = 0; i < steps; i++) { arc_physics_drive(w, v, throttle, steer, hand); arc_physics_step(w, V094_DT); } }
static void v1063_init(void) {
    arc_hull h = v1063_shape(); arc_quat no = { 0, 0, 0, 1 }; arc_vehicle_desc z; memset(&z, 0, sizeof z); int b; arc_v3 up = arc_v3_make(0, 0.36f, 0);
    arc_physics w = v094_ground(); int box = arc_physics_add(w, &(arc_body_desc){ .type = ARC_BODY_STATIC, .shape = ARC_SHAPE_BOX, .size = { 1, 1, 1 }, .pos = { 50, 1, 0 } });
    CHECK(!arc_physics_add_vehicle(w, &z) && !arc_physics_add_vehicle(w, &(arc_vehicle_desc){ .body = box, .wheels = 4 }) && !arc_physics_wheel(w, 1, 0, NULL) && arc_physics_vehicle(w, 7).wheels == 0);
    /* dropped, it stands with its wheels where the description put them, the load on all four, and sleeps */
    int v = v1063_car(w, h, arc_v3_make(0, 1, 0), no, z, &b); CHECK(v == 1); v094_run(w, 5); arc_wheel_state s[4]; float load = 0, most = 0; for (int i = 0; i < 4; i++) { CHECK(arc_physics_wheel(w, v, i, &s[i])); load += s[i].load; most = fmaxf(most, s[i].load); }
    arc_vehicle_state st = arc_physics_vehicle(w, v); arc_m4 m = arc_physics_wheel_matrix(w, v, 0);
    CHECK(fabsf(arc_physics_pos(w, b).y - 0.35f) < 0.005f && st.on_ground == 4 && st.body == b && st.upright > 0.9999f && fabsf(load - 1200 * 9.81f) < 120 && most < 3400 && arc_physics_sleeping(w, b));
    CHECK(fabsf(m.m[12] - 0.8f) < 0.01f && fabsf(m.m[13] - 0.35f) < 0.01f && fabsf(m.m[14] - 1.3f) < 0.01f);
    /* it goes forward (+z) and straight, no faster than its top speed; brakes at about 1 g; reverses; rolls to a stop */
    int n = 0; while (arc_physics_vehicle(w, v).speed < 27.78f && n < 900) { v1063_go(w, v, 1, 0, 0, 1); n++; } CHECK(n > 240 && n < 480 && fabsf(arc_physics_pos(w, b).x) < 0.01f && arc_physics_pos(w, b).z > 50);
    v1063_go(w, v, 1, 0, 0, 1800); st = arc_physics_vehicle(w, v); CHECK(st.speed > 42 && st.speed < 45.5f && st.gear == 5 && st.revs > 0.9f);
    v1063_go(w, v, 0, 0, 0, 1); arc_physics_set_vel(w, b, arc_v3_make(0, 0, 25), arc_v3_make(0, 0, 0)); float z0 = arc_physics_pos(w, b).z; n = 0; while (arc_physics_vehicle(w, v).speed > 1 && n < 600) { v1063_go(w, v, -1, 0, 0, 1); n++; } CHECK(n > 120 && n < 220 && arc_physics_pos(w, b).z - z0 < 45);
    v1063_go(w, v, -1, 0, 0, 300); st = arc_physics_vehicle(w, v); CHECK(st.speed < -5 && st.speed > -14 && st.gear == -1); v1063_go(w, v, 0, 0, 0, 1500); CHECK(fabsf(arc_physics_vehicle(w, v).speed) < 0.05f);
    arc_physics_remove(w, b); CHECK(arc_physics_vehicle(w, v).wheels == 0); arc_physics_destroy(w);
    /* bends: right is right (-x), level, about the grip's 1.1 g at speed and never more; steady (the last second turns evenly) */
    for (int k = 0; k < 3; k++) {
        float sp = k == 0 ? 8.0f : k == 1 ? 20.0f : 40.0f; w = v094_ground(); v = v1063_car(w, h, up, no, z, &b); arc_physics_set_vel(w, b, arc_v3_make(0, 0, sp), arc_v3_make(0, 0, 0)); float lo = 9, hi = -9;
        for (int i = 0; i < 300; i++) { v1063_go(w, v, arc_physics_vehicle(w, v).speed < sp ? 0.7f : 0, 1, 0, 1); if (i == 20) CHECK(arc_physics_pos(w, b).x < 0 && arc_physics_ang_vel(w, b).y < -0.05f); if (i > 240) { float y = arc_physics_ang_vel(w, b).y; lo = fminf(lo, y); hi = fmaxf(hi, y); } }
        st = arc_physics_vehicle(w, v); float g = fabsf(st.speed * hi) / 9.81f; if (!(g > 0.6f && g < 1.15f && hi - lo < 0.15f * -lo && st.upright > 0.99f)) printf("ARC note bend at %.0f m/s: %.2f g, turning %.3f..%.3f, upright %.3f\n", sp, g, lo, hi, st.upright);
        CHECK(g > 0.6f && g < 1.15f && hi - lo < 0.15f * -lo && st.upright > 0.99f && st.on_ground == 4); arc_physics_destroy(w);
    }
    /* the handbrake breaks the back loose: it turns much farther round, on its wheels */
    float yaw[2]; for (int k = 0; k < 2; k++) { w = v094_ground(); v = v1063_car(w, h, up, no, z, &b); arc_physics_set_vel(w, b, arc_v3_make(0, 0, 18), arc_v3_make(0, 0, 0)); yaw[k] = 0; for (int i = 0; i < 90; i++) { v1063_go(w, v, 0, 1, (float)k, 1); yaw[k] += arc_physics_ang_vel(w, b).y * V094_DT; } CHECK(arc_physics_vehicle(w, v).upright > 0.95f); arc_physics_destroy(w); }
    CHECK(yaw[1] < yaw[0] - 1 && yaw[1] < -1.6f);
    /* a slope of 23 degrees: it holds itself, asleep, and climbs when asked */
    { arc_v3 nn = arc_v3_make(0, arc_cosf(0.4f), -arc_sinf(0.4f)); w = arc_physics_create(NULL); arc_physics_add_plane(w, nn, 0); v = v1063_car(w, h, arc_v3_scale(nn, 0.36f), arc_quat_axis_angle(arc_v3_make(1, 0, 0), -0.4f), z, &b); v094_run(w, 2); arc_v3 p = arc_physics_pos(w, b); v094_run(w, 10);
      CHECK(arc_v3_dist(p, arc_physics_pos(w, b)) < 0.005f && arc_physics_sleeping(w, b)); v1063_go(w, v, 1, 0, 0, 180); CHECK(arc_physics_vehicle(w, v).speed > 3 && arc_physics_pos(w, b).y > p.y + 2); arc_physics_destroy(w); }
    /* over a 12 cm kerb it hardly slows; off a ramp it flies and lands on its wheels; a crate is pushed along; ice gives little */
    w = v094_ground(); arc_physics_add(w, &(arc_body_desc){ .type = ARC_BODY_STATIC, .shape = ARC_SHAPE_BOX, .size = { 5, 0.06f, 3 }, .pos = { 0, 0.06f, 12 } }); arc_v3 rp[6] = { { -3, 0, 0 }, { 3, 0, 0 }, { -3, 0, 6 }, { 3, 0, 6 }, { -3, 1.6f, 6 }, { 3, 1.6f, 6 } }; arc_hull ramp = arc_hull_create(rp, 6);
    arc_physics_add(w, &(arc_body_desc){ .type = ARC_BODY_STATIC, .shape = ARC_SHAPE_HULL, .hull = ramp, .pos = { 0, 0, 30 } }); v = v1063_car(w, h, up, no, z, &b); arc_physics_set_vel(w, b, arc_v3_make(0, 0, 18), arc_v3_make(0, 0, 0)); float slow = 99, top = 0, lean = 1; int air = 0;
    for (int i = 0; i < 300; i++) { v1063_go(w, v, 0.4f, 0, 0, 1); st = arc_physics_vehicle(w, v); float y = arc_physics_pos(w, b).y; if (arc_physics_pos(w, b).z < 25) slow = fminf(slow, st.speed); air += st.on_ground == 0; top = fmaxf(top, y); lean = fminf(lean, st.upright); }
    CHECK(slow > 16.5f && top > 2 && air > 30 && lean > 0.9f && st.on_ground == 4 && fabsf(arc_physics_pos(w, b).y - 0.35f) < 0.03f); arc_physics_destroy(w);
    w = v094_ground(); int crate = arc_physics_add(w, &(arc_body_desc){ .shape = ARC_SHAPE_BOX, .size = { 0.5f, 0.5f, 0.5f }, .pos = { 0, 0.5f, 8 }, .mass = 80 }); v = v1063_car(w, h, up, no, z, &b); v1063_go(w, v, 1, 0, 0, 180); CHECK(arc_physics_pos(w, crate).z > 15 && arc_physics_pos(w, b).z > 13); arc_physics_destroy(w);
    w = v094_ground(); v = v1063_car(w, h, up, no, z, &b); for (int i = 0; i < 4; i++) arc_physics_wheel_grip(w, v, i, 0.1f); v1063_go(w, v, 1, 0, 0, 120); CHECK(arc_physics_vehicle(w, v).speed < 2); arc_physics_destroy(w);
    /* 0.10.65 at 90 km/h: letting go of the throttle, or braking, in a bend turns the car and does not spin it; without stability control the same lift slides it far more; the handbrake still slides it */
    for (int m = 0; m < 4; m++) {
        arc_vehicle_desc q = z; q.stability = m == 2 ? -1.0f : 0; w = v094_ground(); v = v1063_car(w, h, up, no, q, &b); v094_run(w, 0.5f); arc_physics_set_vel(w, b, arc_v3_make(0, 0, 25), arc_v3_make(0, 0, 0)); float most = 0;
        for (int i = 0; i < 90; i++) { v1063_go(w, v, i < 30 ? 1.0f : m == 1 ? -1.0f : 0, 1, m == 3 && i < 30 ? 1.0f : 0, 1); st = arc_physics_vehicle(w, v); if (st.speed > 4 || st.speed < -4) most = fmaxf(most, fabsf(arc_atan2f(st.slide, st.speed))); }
        CHECK(m < 2 ? most < 0.1f : m == 2 ? most > 0.15f : most > 0.35f); if (m < 2) CHECK(arc_physics_matrix(w, b).m[8] < -0.35f); arc_physics_destroy(w);
    }
    /* 0.10.66 drifting: a tug on the handbrake in a bend, then the throttle holds the slide; against it, it swings over; off the throttle, straight. Not without the handbrake, nor with .drift below 0 */
    for (int m = 0; m < 3; m++) {
        arc_vehicle_desc q = z; if (m == 2) q.drift = -1; w = v094_ground(); v = v1063_car(w, h, up, no, q, &b); v094_run(w, 0.5f); arc_physics_set_vel(w, b, arc_v3_make(0, 0, 20), arc_v3_make(0, 0, 0)); v1063_go(w, v, 1, 1, m == 1 ? 0.0f : 1.0f, 20); v1063_go(w, v, 1, 1, 0, 160); st = arc_physics_vehicle(w, v);
        if (m) CHECK(st.drift == 0 && fabsf(st.slide) < 2);
        else {
            CHECK(st.drift > 0.45f && st.drift < 0.95f && st.speed > 5 && st.slide < -3); v1063_go(w, v, 1, -1, 0, 100); st = arc_physics_vehicle(w, v); CHECK(st.drift < -0.4f && st.drift > -0.95f && st.speed > 5);
            v1063_go(w, v, 0, 0, 0, 60); st = arc_physics_vehicle(w, v); CHECK(st.drift == 0 && fabsf(st.slide) < 0.6f);
        }
        arc_physics_destroy(w);
    }
    arc_vehicle_desc wild = z; wild.no_assist = true; wild.pull = 1.5f; wild.power = 300; w = v094_ground(); v = v1063_car(w, h, up, no, wild, &b); v1063_go(w, v, 1, 0, 0, 60); CHECK(arc_physics_vehicle(w, v).slip > 5); arc_physics_destroy(w);
    /* its weight presses on what it stands on: a loose plate on the ground takes it, and a lift carries it */
    w = v094_ground(); int lift = arc_physics_add(w, &(arc_body_desc){ .type = ARC_BODY_KINEMATIC, .shape = ARC_SHAPE_BOX, .size = { 2, 0.1f, 3 }, .pos = { 0, 0.1f, 0 } }); v = v1063_car(w, h, arc_v3_make(0, 0.57f, 0), no, z, &b);
    for (int i = 0; i < 180; i++) { arc_physics_move_kinematic(w, lift, arc_v3_make(0, 0.1f + (float)i * 0.01f, 0), no); arc_physics_step(w, V094_DT); } CHECK(arc_physics_wheel(w, v, 0, &s[0]) && s[0].body == lift && fabsf(arc_physics_pos(w, b).y - (0.2f + 1.79f + 0.35f)) < 0.03f); arc_physics_destroy(w);
    /* triangles and a saved state: over bumpy ground with friends, the same again after a load; removing a vehicle leaves the body */
    w = arc_physics_create(NULL); v1062_floor(w, 30, 1.7f, true); int v2, b2; v = v1063_car(w, h, arc_v3_make(-20, 1.5f, -20), no, z, &b); v2 = v1063_car(w, h, arc_v3_make(-14, 1.5f, -20), no, z, &b2); CHECK(v2 == 2);
    for (int i = 0; i < 90; i++) { arc_physics_drive(w, v2, 0.8f, -0.3f, 0); v1063_go(w, v, 1, 0.3f, 0, 1); } size_t size = arc_physics_save(w, NULL, 0); uint8_t *one = (uint8_t *)malloc(size), *two = (uint8_t *)malloc(size * 2), *three = (uint8_t *)malloc(size * 2); arc_physics_save(w, one, size);
    v1063_go(w, v, 1, -0.5f, 0, 200); size_t e1 = arc_physics_save(w, NULL, 0); if (e1 <= size * 2) arc_physics_save(w, two, e1); CHECK(arc_physics_load(w, one, size) && !arc_physics_load(w, one, size - 4)); v1063_go(w, v, 1, -0.5f, 0, 200);
    CHECK(arc_physics_save(w, NULL, 0) == e1 && e1 <= size * 2); if (e1 <= size * 2) { arc_physics_save(w, three, e1); CHECK(!memcmp(two, three, e1)); } free(one); free(two); free(three);
    arc_v3 p1 = arc_physics_pos(w, b); CHECK(p1.y > -0.2f && arc_physics_vehicle(w, v).on_ground >= 2); arc_physics_remove_vehicle(w, v); CHECK(arc_physics_vehicle(w, v).wheels == 0 && arc_physics_vehicle(w, v2).wheels == 4); v094_run(w, 0.5f); CHECK(arc_physics_pos(w, b).y < p1.y + 1); arc_physics_destroy(w);
    arc_hull_destroy(h); arc_hull_destroy(ramp);
}

/* ARC 0.10.94 self-test: a boat's wake and its spray. (How it looks: templates/outdoors.) Included by test_core.c */
static void v1094_tick(int f) {
    if (f != 18) return;
    arc_water sea = arc_water_default(); sea.x0 = sea.z0 = -100; sea.x1 = sea.z1 = 100; arc_wake w = arc_wake_create(&(arc_wake_desc){ .length = 5, .seconds = 2 }); CHECK(w.id && arc_wake_points(w) == 0);
    arc_v3 p = { 0, 0, 0 }; int before = arc_particle_count(); for (int i = 0; i < 30; i++) arc_wake_tick(w, &sea, p, 0, 0);
    CHECK(arc_wake_points(w) == 0 && arc_particle_count() == before);   /* lying still */
    for (int i = 0; i < 60; i++) { p.z += 8 * arc_dt(); arc_wake_tick(w, &sea, p, 0, 8); }
    int n = arc_wake_points(w), drops = arc_particle_count(); CHECK(n > 10 && n < 96 && drops > before + 50);
    p.x += 60; arc_wake_tick(w, &sea, p, 0, 8); CHECK(arc_wake_points(w) <= n + 1);   /* somewhere else at once: no foam between */
    for (int i = 0; i < 180; i++) arc_wake_tick(w, &sea, p, 0, 0);
    CHECK(arc_wake_points(w) == 0);   /* it has faded */
    p = arc_v3_make(500, 0, 0); for (int i = 0; i < 60; i++) { p.z += 8 * arc_dt(); arc_wake_tick(w, &sea, p, 0, 8); } CHECK(arc_wake_points(w) == 0);   /* not on the water */
    p = arc_v3_make(0, 0, 0); arc_wake q = arc_wake_create(&(arc_wake_desc){ .spray = -1 }); drops = arc_particle_count(); for (int i = 0; i < 600; i++) { p.x += arc_sinf(0.01f * (float)i) * 20 * arc_dt(); p.z += arc_cosf(0.01f * (float)i) * 20 * arc_dt(); arc_wake_tick(q, &sea, p, 0.01f * (float)i, 20); }
    CHECK(arc_wake_points(q) > 40 && arc_wake_points(q) < 96 && arc_particle_count() == drops); arc_wake_clear(q); CHECK(arc_wake_points(q) == 0);
    arc_water_splash(p, 1); CHECK(arc_particle_count() > drops + 20); arc_wake_destroy(w); arc_wake_destroy(q); arc_wake_tick(w, &sea, p, 0, 5); arc_wake_draw(w, &sea, 1); CHECK(arc_wake_points(w) == 0); arc_particles_clear();
}
